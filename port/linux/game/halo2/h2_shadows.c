/*
H2_SHADOWS.C

Objects' shadows on a converted Halo 2 level (h2_shadows.h).
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "math/real_math.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry_environment.h"
#include "scenario/scenario.h"
#include "structures/structure_bsp_definitions.h"
#include "tag_files/tag_groups.h"
#include "h2_shadows.h"
#include "h2_sun_shadows.h"
#include "h2_cache.h"
#include "cseries/cseries_windows.h"
#include "game/players.h"
#include "objects/objects.h"
#include "render/render.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* (render_epoch.c: changes with every map and game state replaced) */
extern unsigned long halo_map_generation;

/* ---------- constants */

/* (the sun's height the shadows are cast from at least: below it a
shadow longer than about twice the object's height is drawn as if the sun
stood there) */
#define MINIMUM_SUN_ELEVATION_DEGREES 24.0f

/* ---------- structures */

struct environment_vertex_compressed
{
	real_point3d position;
	unsigned long normal;
	unsigned long binormal;
	unsigned long tangent;
	real_point2d texcoord;
};

struct environment_lightmap_vertex_compressed
{
	unsigned long incident_radiosity;
	short lightmap_u;
	short lightmap_v;
};

/* ---------- prototypes */

void platform_log(const char *format, ...);
const char *config_string(const char *name);

/* ---------- globals */

static struct
{
	char level_name[64];        /* the level the sun below is of (h2_shadows_level_resolved) */
	boolean level_sun_found;
	real_vector3d level_sun;    /* toward its sky's light, unit */
	long scenario_index;        /* the scenario level is of (NONE: none yet) */
	boolean level;
	void const *structure;      /* the structure the sun was found in */
	boolean sun_found;
	real_vector3d sun;          /* toward the sun, unit */
} h2_shadows_globals = { "", FALSE, { 0 }, -2, FALSE, NULL, FALSE, { 0 } };

/* ---------- private code */

boolean h2_shadows_retail_rules(void);

/* the level's sun: the lightmap's incident directions (toward the light,
their length its directionality) averaged over the level, each weighted by
its directionality to the fourth - a sunlit vertex's is near 1, the shade's
and the bounce's near 0 - and only those that look up */
static void h2_shadows_find_sun(
	struct structure_bsp *structure)
{
	double sum[3] = { 0.0, 0.0, 0.0 }, weight = 0.0;
	long vertices = 0;
	short l, m;

	h2_shadows_globals.structure = structure;
	h2_shadows_globals.sun_found = FALSE;
	for (l = 0; l < structure->lightmaps.count; l++)
	{
		struct structure_lightmap *lightmap = TAG_BLOCK_GET_ELEMENT(&structure->lightmaps, l, struct structure_lightmap);

		if (lightmap->bitmap_index == NONE)
			continue;
		for (m = 0; m < lightmap->materials.count; m++)
		{
			struct structure_material *material = TAG_BLOCK_GET_ELEMENT(&lightmap->materials, m, struct structure_material);
			struct environment_lightmap_vertex_compressed const *lightmap_vertices;
			long v;

			if (!material->compressed_vertex_data.address || material->vertices.count <= 0 ||
				(material->vertices.type != _rasterizer_vertex_type_environment_uncompressed &&
					material->vertices.type != _rasterizer_vertex_type_environment_compressed))
				continue;
			lightmap_vertices = (struct environment_lightmap_vertex_compressed const *)
				((struct environment_vertex_compressed const *)xbox_pointer(material->compressed_vertex_data.address) + material->vertices.count);
			for (v = 0; v < material->vertices.count; v++)
			{
				real_vector3d incident;
				double length, w;

				environment_lightmap_vertex_compressed_get_incident_radiosity(&lightmap_vertices[v], &incident);
				length = sqrt(incident.i * incident.i + incident.j * incident.j + incident.k * incident.k);
				if (length < 0.5 || incident.k <= 0.0f)
					continue;
				w = length * length * length * length;
				sum[0] += incident.i / length * w;
				sum[1] += incident.j / length * w;
				sum[2] += incident.k / length * w;
				weight += w;
				vertices++;
			}
		}
	}
	if (weight > 0.0)
	{
		double length = sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);

		/* (the directions agree: their mean is long - one sun, not light
		from every side) */
		if (length / weight > 0.5)
		{
			h2_shadows_globals.sun.i = (real)(sum[0] / length);
			h2_shadows_globals.sun.j = (real)(sum[1] / length);
			h2_shadows_globals.sun.k = (real)(sum[2] / length);
			h2_shadows_globals.sun_found = TRUE;
		}
		platform_log("h2 shadows: the sun from %ld lightmap vertices: yaw %.1f pitch %.1f, agreement %.2f%s",
			vertices, atan2(sum[1], sum[0]) * 180.0 / M_PI, asin(sum[2] / length) * 180.0 / M_PI, length / weight,
			h2_shadows_globals.sun_found ? "" : " (too little: each object's own direction)");
	}
	else
	{
		platform_log("h2 shadows: no directional light in the lightmap: each object's own direction");
	}
}

/* whether the level loaded is the one whose sun was resolved */
static boolean h2_shadows_level_is_resolved(
	void)
{
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char const *leaf = scenario ? strrchr(scenario, '\\') : NULL;

	return leaf && !strcmp(leaf + 1, h2_shadows_globals.level_name);
}

/* ---------- public code */

/* (rasterizer_xbox_water.c: the level's sun, toward it, unit - the sea's
specular glitter; FALSE if none was found yet) */
boolean h2_shadows_sun_get(
	real_vector3d *toward)
{
	if (!h2_shadows_globals.sun_found)
		return FALSE;
	*toward = h2_shadows_globals.sun;
	return TRUE;
}

boolean h2_shadows_level_sun(
	real_vector3d *toward)
{
	struct structure_bsp *structure;

	if (h2_shadows_globals.level_sun_found && h2_shadows_level_is_resolved())
	{
		*toward = h2_shadows_globals.level_sun;
		return TRUE;
	}
	if ((structure = global_structure_bsp_get()) != NULL && structure != h2_shadows_globals.structure)
		h2_shadows_find_sun(structure);
	if (structure && h2_shadows_globals.sun_found)
	{
		*toward = h2_shadows_globals.sun;
		return TRUE;
	}
	return FALSE;
}

boolean h2_shadows_sun_from_cache(
	struct h2_cache *cache,
	float *yaw,
	float *pitch)
{
	struct h2_cache_tag scenario, sky;
	unsigned long skies, lights;
	long count;
	float const *angles;

	/* (the scenario's skies at 0x08, a reference each; a sky's lights at
	0x78, each one's direction at 0x0C: yaw then pitch, radians - the
	sky layout checked on Zanzibar's: 168 and 36 degrees) */
	if (!cache ||
		!h2_cache_tag_get(cache, h2_cache_scenario_tag(cache), &scenario) ||
		!h2_cache_block(cache, scenario.address + 0x08, 8, &count, &skies) || count < 1 ||
		!h2_cache_tag_get(cache, h2_cache_reference(cache, skies), &sky) ||
		!h2_cache_block(cache, sky.address + 0x78, 0x14, &count, &lights) || count < 1 ||
		!(angles = h2_cache_at(cache, lights + 0x0C, 8)) ||
		!(angles[0] == angles[0]) || !(angles[1] == angles[1]) || angles[1] <= 0.0f || angles[1] > 1.6f)
	{
		return FALSE;
	}
	*yaw = angles[0];
	*pitch = angles[1];
	return TRUE;
}

void h2_shadows_level_resolved(
	char const *maps_directory,
	char const *name,
	char const *level_path)
{
	char why[128];
	struct h2_cache *cache;
	float yaw = 0.0f, pitch = 0.0f;

	/* (piece E, DESIGN.md: the sun from the MCC map alone, never from a
	level file's header - a level with no file, HALO_H2_DIRECT, passes no
	path and got no sun at all: its objects' shadows and the sea's glitter
	went, the main menu's scene drawn a little unlike the made level's. One
	way for both: level_path is not read) */
	(void)level_path;
	snprintf(h2_shadows_globals.level_name, sizeof(h2_shadows_globals.level_name), "%s", name ? name : "");
	h2_shadows_globals.level_sun_found = FALSE;
	h2_shadows_globals.structure = NULL;
	if (!name || !maps_directory)
		return;
	cache = h2_cache_open(maps_directory, name, why, sizeof(why));
	if (!cache)
	{
		platform_log("h2 shadows: %s.map cannot be read for its sun: %s", name, why);
		return;
	}
	h2_shadows_globals.level_sun_found = h2_shadows_sun_from_cache(cache, &yaw, &pitch);
	h2_cache_close(cache);
	if (h2_shadows_globals.level_sun_found)
	{
		h2_shadows_globals.level_sun.i = cosf(pitch) * cosf(yaw);
		h2_shadows_globals.level_sun.j = cosf(pitch) * sinf(yaw);
		h2_shadows_globals.level_sun.k = sinf(pitch);
		platform_log("h2 shadows: %s: the sun at yaw %.1f, pitch %.1f (its sky's light, from its map)", name,
			yaw * 180.0f / (float)M_PI, pitch * 180.0f / (float)M_PI);
	}
	else
		platform_log("h2 shadows: %s: no sun in its sky", name);
}

short h2_shadows_tier(
	void)
{
	static unsigned long settings_seen;
	static short tier = -1;
	extern volatile unsigned long halo_settings_generation;

	if (tier < 0 || settings_seen != halo_settings_generation)
	{
		char const *setting = getenv("HALO_H2_SHADOWS");

		settings_seen = halo_settings_generation;
		if (!setting || !*setting)
			setting = config_string("halo2.shadows");
		if (setting && !strcmp(setting, "full"))
			tier = _h2_shadows_full;
		else if (setting && !strcmp(setting, "cheap"))
			tier = _h2_shadows_cheap;
		else if (setting && !strcmp(setting, "stencil"))
			tier = _h2_shadows_stencil;
		else if (setting && !strcmp(setting, "off"))
			tier = _h2_shadows_off;
		else if (setting && !strcmp(setting, "auto"))
		{
			/* (the Vita's default: the graphics profile's Object shadows row
			(HALO_VITA_SHADOWS: 0 none, 1 near only, 2 all) decides for a
			Halo 2 level as it does for a Halo CE map - none, else this
			engine's own, the cheap tier; the row's near-only distance
			(render_objects.c) applies to both) */
			char const *row = getenv("HALO_VITA_SHADOWS");

			tier = row && *row && atoi(row) <= 0 ? _h2_shadows_off : _h2_shadows_cheap;
		}
		else
		{
			/* (the desktop's GL renderer alone, until the Vita's GXM, its
			null build's and Android's GLES are seen drawing them) */
#if defined(HALO_VITA) || defined(HALO_GXM_NULL) || defined(HALO_ANDROID)
			tier = _h2_shadows_off;
#else
			tier = _h2_shadows_full;
#endif
		}
	}
	return tier;
}

boolean h2_shadows_level(
	void)
{
	static unsigned long generation;

	/* (the map's generation too: consecutive maps' scenarios can have the
	same tag index, and the structure kept would be the map gone's) */
	if (h2_shadows_globals.scenario_index != global_scenario_index || generation != halo_map_generation)
	{
		char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

		h2_shadows_globals.scenario_index = global_scenario_index;
		generation = halo_map_generation;
		/* (a converted level's scenario is h2\<name>...: h2_level.c) */
		h2_shadows_globals.level = scenario && !strncmp(scenario, "h2\\", 3);
		h2_shadows_globals.structure = NULL;
	}
	return h2_shadows_globals.level;
}

short h2_shadows_active(
	void)
{
	return h2_shadows_level() ? h2_shadows_tier() : _h2_shadows_off;
}

/* ---------- the shadows of a view: four at most, faded by distance

Halo 2 draws four objects' shadows a view at most: the view's own player's
first, then the largest on screen. One that falls out of the four fades out
and one that comes in fades in, in about twenty frames of a thirtieth; a
new object's starts where it belongs. A shadow also fades with distance:
from the model's level of detail distance its tag chooses (the fade's
start, kept as a level loads: h2_shadows_fade_set) over seven times the
object's radius, and at a tenth and less it is gone. The rules follow
Kirk's Halo 2 decompilation (behavior only).
Halo 2's own rules, so with the full tier (halo2.shadows, the computers'
default) whatever the sun shadows; HALO_H2_SHADOW_CAP=0: no limit,
HALO_H2_SHADOW_FADE=0: no distance fade. The cheap tier draws them as this
engine draws a Halo CE map's, every one */

enum
{
	H2_SHADOWS_VIEWS = 4,
	H2_SHADOWS_VIEW_OBJECTS = 32,
	H2_SHADOWS_VIEW_LIMIT = 4,
	H2_SHADOWS_FADES = 96,
};

struct h2_shadows_view_object
{
	long object_index;
	float score;
	float alpha;
	float velocity;
};

static struct
{
	boolean active;
	unsigned long generation;
	unsigned long milliseconds;
	long first_person_object;   /* (the view's own body, not drawn: NONE for none) */
	short count;
	struct h2_shadows_view_object objects[H2_SHADOWS_VIEW_OBJECTS];
} h2_shadows_views[H2_SHADOWS_VIEWS];

static struct
{
	unsigned long generation;
	short count;
	struct
	{
		long definition_index;
		float start;
	} fades[H2_SHADOWS_FADES];
} h2_shadows_fades;

static boolean h2_shadows_setting(
	char const *name,
	int *setting)
{
	if (*setting < 0)
	{
		char const *value = getenv(name);

		*setting = !value || atoi(value) != 0;
	}
	return *setting != 0;
}

static long h2_shadows_root(
	long object_index)
{
	short depth;

	for (depth = 0; depth < 8; depth++)
	{
		struct object_datum *object = object_get(object_index);

		if (object->object.parent_object_index == NONE)
			break;
		object_index = object->object.parent_object_index;
	}
	return object_index;
}

void h2_shadows_fade_set(
	long definition_index,
	float start)
{
	if (h2_shadows_fades.generation != halo_map_generation)
	{
		h2_shadows_fades.generation = halo_map_generation;
		h2_shadows_fades.count = 0;
	}
	if (start >= 0.0f && h2_shadows_fades.count < H2_SHADOWS_FADES)
	{
		h2_shadows_fades.fades[h2_shadows_fades.count].definition_index = definition_index;
		h2_shadows_fades.fades[h2_shadows_fades.count].start = start;
		h2_shadows_fades.count++;
	}
}

/* an object's shadow by its distance from the view: 1 whole, 0 none */
static float h2_shadows_distance_alpha(
	long object_index)
{
	static int setting = -1;
	struct object_datum *object = object_get(object_index);
	short k;

	if (!h2_shadows_retail_rules() || !h2_shadows_setting("HALO_H2_SHADOW_FADE", &setting) ||
		h2_shadows_fades.generation != halo_map_generation)
	{
		return 1.0f;
	}
	for (k = 0; k < h2_shadows_fades.count; k++)
	{
		if (h2_shadows_fades.fades[k].definition_index == object->definition_index)
		{
			real distance = distance3d(&render.camera.position, &object->object.bounding_sphere_center);
			real width = object_definition_get(object->definition_index)->object.bounding_radius * 7.0f;
			real alpha;

			if (distance <= h2_shadows_fades.fades[k].start)
				return 1.0f;
			alpha = width > 0.0f ? 1.0f - (distance - h2_shadows_fades.fades[k].start) / width : 0.0f;
			return alpha <= 0.095f ? 0.0f : alpha;
		}
	}
	return 1.0f;
}

void h2_shadows_view_begin(
	long const *object_indices,
	short object_count,
	float (*object_pixels)(long object_index),
	unsigned char (*object_is_first_person)(long object_index))
{
	static int setting = -1;
	short window = render.window_index;
	struct h2_shadows_view_object found[H2_SHADOWS_VIEW_OBJECTS];
	short found_count = 0, i, k;
	long player_index, player_unit = NONE;
	unsigned long now;
	float frames;

	if (window < 0 || window >= H2_SHADOWS_VIEWS)
		return;
	h2_shadows_views[window].active = h2_shadows_retail_rules() && h2_shadows_setting("HALO_H2_SHADOW_CAP", &setting);
	if (!h2_shadows_views[window].active)
		return;
	if (h2_shadows_views[window].generation != halo_map_generation)
	{
		h2_shadows_views[window].generation = halo_map_generation;
		h2_shadows_views[window].count = 0;
	}
	now = system_milliseconds();
	frames = (float)(now - h2_shadows_views[window].milliseconds) * 0.03f;
	frames = frames < 0.0f ? 0.0f : frames > 3.0f ? 3.0f : frames;
	h2_shadows_views[window].milliseconds = now;
	h2_shadows_views[window].first_person_object = NONE;
	player_index = local_player_get_player_index(render.local_player_index);
	if (player_index != NONE)
		player_unit = player_get(player_index)->unit_index;
	/* the objects that could cast one, the largest on screen first (a child
	has its parent's; the view's own body in first person is not drawn) */
	for (i = 0; i < object_count; i++)
	{
		struct object_datum *object = object_get(object_indices[i]);
		struct h2_shadows_view_object candidate;

		if (TEST_FLAG(object->object.flags, _object_shadowless_bit) || object->object.parent_object_index != NONE)
			continue;
		if (object_is_first_person(object_indices[i]))
		{
			h2_shadows_views[window].first_person_object = object_indices[i];
			continue;
		}
		candidate.object_index = object_indices[i];
		candidate.score = object_indices[i] == player_unit ? 1e30f : object_pixels(object_indices[i]);
		candidate.alpha = candidate.velocity = 0.0f;
		for (k = found_count; k > 0 && found[k - 1].score < candidate.score; k--)
		{
			if (k < H2_SHADOWS_VIEW_OBJECTS)
				found[k] = found[k - 1];
		}
		if (k < H2_SHADOWS_VIEW_OBJECTS)
		{
			found[k] = candidate;
			if (found_count < H2_SHADOWS_VIEW_OBJECTS)
				found_count++;
		}
	}
	for (i = 0; i < found_count; i++)
	{
		float target = i < H2_SHADOWS_VIEW_LIMIT ? 1.0f : 0.0f;

		found[i].alpha = target;
		for (k = 0; k < h2_shadows_views[window].count; k++)
		{
			struct h2_shadows_view_object const *before = &h2_shadows_views[window].objects[k];

			if (before->object_index == found[i].object_index)
			{
				found[i].alpha = before->alpha;
				found[i].velocity = before->velocity;
				if (found[i].alpha != target)
				{
					found[i].velocity += 0.005f * frames;
					found[i].alpha += (target > found[i].alpha ? 1.0f : -1.0f) * found[i].velocity * frames;
					if ((target > 0.5f && found[i].alpha >= 1.0f) || (target < 0.5f && found[i].alpha <= 0.0f))
					{
						found[i].alpha = target;
						found[i].velocity = 0.0f;
					}
				}
				else
				{
					found[i].velocity = 0.0f;
				}
				break;
			}
		}
	}
	csmemcpy(h2_shadows_views[window].objects, found, sizeof(found[0]) * found_count);
	h2_shadows_views[window].count = found_count;
}

static boolean h2_shadows_split_screen_kept(
	void)
{
	static int setting = -1;

	if (setting < 0)
	{
		char const *value = getenv("HALO_H2_SPLIT_SCREEN_SHADOWS");

		setting = !value || !*value || atoi(value) != 0;
	}
	return setting != 0;
}

static float h2_shadows_view_alpha_kept(
	long object_index);

/* (display.lighting "max": an object the sun's shadow map covers casts
none of these, h2_sun_shadows.h) */
float h2_shadows_view_alpha(
	long object_index,
	struct render_lighting const *lighting)
{
	float share = h2_sun_shadows_projected_share(h2_shadows_root(object_index), lighting);

	return share > 0.0f ? share * h2_shadows_view_alpha_kept(object_index) : 0.0f;
}

static float h2_shadows_view_alpha_kept(
	long object_index)
{
	short window = render.window_index;
	long root_index;
	float alpha;
	short k;

	/* (split screen: the Xbox game draws no object's shadow when two or
	more views share the screen - its split-screen detail turns the shadows
	off with the passes before and after the lights, to save the Xbox's
	frame time (Kirk's Halo 2 decompilation). A look, not a rule of play:
	here they are kept in every view. HALO_H2_SPLIT_SCREEN_SHADOWS=0: none
	in split screen, as the Xbox) */
	if (local_player_count() > 1 && h2_shadows_level() && !h2_shadows_split_screen_kept())
		return 0.0f;
	/* (halo2.shadows "off": no object casts one on a Halo 2 level) */
	if (h2_shadows_active() == _h2_shadows_off && h2_shadows_level())
		return 0.0f;
	if (!h2_shadows_retail_rules())
		return 1.0f;
	root_index = h2_shadows_root(object_index);
	alpha = h2_shadows_distance_alpha(root_index);
	if (window < 0 || window >= H2_SHADOWS_VIEWS || !h2_shadows_views[window].active)
		return alpha;
	for (k = 0; k < h2_shadows_views[window].count; k++)
	{
		if (h2_shadows_views[window].objects[k].object_index == root_index)
			return alpha * h2_shadows_views[window].objects[k].alpha;
	}
	/* (a child of an object that is not ranked - one that casts none of its
	own, or the view's own body - keeps its shadow as before; any other is
	past the view's list) */
	return root_index != object_index && (root_index == h2_shadows_views[window].first_person_object ||
		TEST_FLAG(object_get(root_index)->object.flags, _object_shadowless_bit)) ? alpha : 0.0f;
}

boolean h2_shadows_retail_rules(
	void)
{
	short tier = h2_shadows_active();

	return tier == _h2_shadows_full || tier == _h2_shadows_stencil;
}

/* whether HALO_H2_SHADOW_DIRECTION_OLD=1 asks for this engine's old
direction */
static boolean h2_shadows_direction_old(
	void)
{
	static int old = -1;

	if (old < 0)
		old = getenv("HALO_H2_SHADOW_DIRECTION_OLD") && atoi(getenv("HALO_H2_SHADOW_DIRECTION_OLD")) != 0;
	return old != 0;
}

void h2_shadows_retail_direction(
	float shadow_vector[3],
	float const incident[3])
{
	double length;
	float down[3];

	/* (Halo 2's own: its object lighting record's first direction, the
	lightmap's incident direction at the object turned down, its z no
	higher than -0.75 and the vector made unit again only then - 28
	degrees of sun cast at about 40 (Kirk's Halo 2 decompilation, behavior only).
	This engine's kept a Halo CE map's: the horizontal part shortened by the
	light's directionality, 45 degrees at the lowest.
	HALO_H2_SHADOW_DIRECTION_OLD=1: that one) */
	if (h2_shadows_direction_old() || !h2_shadows_retail_rules())
		return;
	length = sqrt((double)incident[0] * incident[0] + (double)incident[1] * incident[1] + (double)incident[2] * incident[2]);
	if (length < 1e-4)
		return;
	down[0] = (float)(-incident[0] / length);
	down[1] = (float)(-incident[1] / length);
	down[2] = (float)(-incident[2] / length);
	if (down[2] > -0.75f)
	{
		double unit;

		down[2] = -0.75f;
		unit = sqrt((double)down[0] * down[0] + (double)down[1] * down[1] + (double)down[2] * down[2]);
		down[0] = (float)(down[0] / unit);
		down[1] = (float)(down[1] / unit);
		down[2] = (float)(down[2] / unit);
	}
	shadow_vector[0] = down[0];
	shadow_vector[1] = down[1];
	shadow_vector[2] = down[2];
}

boolean h2_shadows_sun(
	void)
{
	static unsigned long settings_seen;
	static int setting = -1;
	extern volatile unsigned long halo_settings_generation;

	/* (the LIGHTING row's "max", display.lighting - the one setting of
	every title's: the sun's shadows join its per-pixel light and glow;
	HALO_H2_SUN_SHADOWS=1 or 0 decides instead) */
	if (setting < 0 || settings_seen != halo_settings_generation)
	{
		char const *value = getenv("HALO_H2_SUN_SHADOWS");

		settings_seen = halo_settings_generation;
		if (value && *value)
			setting = atoi(value) != 0;
		else
			setting = !strcmp(config_string("display.lighting"), "max");
	}
	return setting && h2_shadows_active() == _h2_shadows_full;
}

float h2_shadows_sun_softness(
	void)
{
	return h2_shadows_sun() ? h2_shadows_softness() : 0.0f;
}

boolean h2_shadows_object(
	float shadow_vector[3],
	float shadow_color[3])
{
	struct structure_bsp *structure;
	real_vector3d down;
	real horizontal, minimum_vertical;

	if (!h2_shadows_sun())
		return FALSE;
	/* (Halo 2's own direction, as at the other levels: the object's
	lighting already carries it (h2_shadows_retail_direction), so its
	shadow falls as long as without "max". Only with the old direction
	asked for is it cast from the level's sun: its sky's light
	(h2_shadows_level_resolved), else the lightmap's directions averaged;
	where neither is found, the object's own incident direction) */
	if (!h2_shadows_direction_old())
	{
		down.i = shadow_vector[0];
		down.j = shadow_vector[1];
		down.k = shadow_vector[2];
	}
	else if (h2_shadows_globals.level_sun_found && h2_shadows_level_is_resolved())
	{
		down.i = -h2_shadows_globals.level_sun.i;
		down.j = -h2_shadows_globals.level_sun.j;
		down.k = -h2_shadows_globals.level_sun.k;
	}
	else if ((structure = global_structure_bsp_get()) != NULL &&
		(structure == h2_shadows_globals.structure || (h2_shadows_find_sun(structure), TRUE)) &&
		h2_shadows_globals.sun_found)
	{
		down.i = -h2_shadows_globals.sun.i;
		down.j = -h2_shadows_globals.sun.j;
		down.k = -h2_shadows_globals.sun.k;
	}
	else
	{
		down.i = shadow_vector[0];
		down.j = shadow_vector[1];
		down.k = shadow_vector[2];
	}
	minimum_vertical = sinf(MINIMUM_SUN_ELEVATION_DEGREES * (real)M_PI / 180.0f);
	horizontal = sqrtf(down.i * down.i + down.j * down.j);
	if (-down.k < minimum_vertical && horizontal > 1e-4f)
	{
		real scale = sqrtf(1.0f - minimum_vertical * minimum_vertical) / horizontal;

		down.i *= scale;
		down.j *= scale;
		down.k = -minimum_vertical;
	}
	normalize3d(&down);
	shadow_vector[0] = down.i;
	shadow_vector[1] = down.j;
	shadow_vector[2] = down.k;
	/* (darker than this engine's, as Halo 2's are: a shadow in the sun
	keeps about a quarter of the ground's light - the MCC frames,
	a Ghost's on Zanzibar's sand - where this engine's kept nearly half;
	one in shade, where the light under the object is less directed, a
	little more than before) */
	{
		float darkness = h2_shadows_darkness();
		int k;

		for (k = 0; k < 3; k++)
		{
			float value = 1.0f - (1.0f - shadow_color[k]) * darkness;

			shadow_color[k] = value < 0.12f ? 0.12f : value > 1.0f ? 1.0f : value;
		}
	}
	return TRUE;
}

float h2_shadows_softness(
	void)
{
	static float softness = -1.0f;

	if (softness < 0.0f)
	{
		char const *setting = getenv("HALO_H2_SHADOW_SOFTNESS");

		softness = setting && atof(setting) >= 0.0 ? (float)atof(setting) : 1.0f;
	}
	return softness;
}

float h2_shadows_darkness(
	void)
{
	static float darkness = -1.0f;

	if (darkness < 0.0f)
	{
		char const *setting = getenv("HALO_H2_SHADOW_DARKNESS");

		darkness = setting && atof(setting) > 0.0 ? (float)atof(setting) : 1.35f;
	}
	return darkness;
}
